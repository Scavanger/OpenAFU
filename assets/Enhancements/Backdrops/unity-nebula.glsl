// SPDX-License-Identifier: GPL-3.0-or-later
// Pink and violet clouds that the camera drifts through; then they part, and the Unity Device hangs in grey mist lit from behind.
// u_progress: seconds. u_sun: the way to the Device.
const vec2 INTO = vec2(.20, .24);    // where the camera drifts to
vec2 px(float x, float y) { return vec2((x - 320.) / 240., (240. - y) / 240.) - INTO; }
float heap(vec2 q, vec2 at, vec2 r) { vec2 v = (q - at) / r; return exp(-dot(v, v)); }
vec4 wide(vec2 p, vec3 dir) {
  float t = u_progress;
  vec3 sum = vec3(0.);
  float T = 1.;
  // the clouds part from the middle outwards, on the upper left and the lower right last
  float last = 1.7 * heap(p, vec2(-.62, .80), vec2(.55, .55)) + 1.1 * heap(p, vec2(.75, -.85), vec2(.75, .5)) + .8 * heap(p, vec2(-1.25, .05), vec2(.4, .5));
  float torn = fbm(vec3(p * 1.5 + 5., 3. + t * .05), 5) - .47;
  float open = t - 7.15 - last * 1.7 - 2.6 * torn;
  for (int i = 0; i < 5; i++) {
    float z = (i == 0 ? .55 : i == 1 ? 1. : i == 2 ? 1.75 : i == 3 ? 2.8 : 4.3) - .088 * (t - 1.5);
    if (z < .06) continue;
    vec2 q = (p - INTO) * z;
    vec3 k = vec3(q * vec2(1.5, 1.05), float(i) * 17.3 + t * .012);   // (the clouds stand a little taller than wide)
    vec3 w = vec3(fbm(k * 1.2 + 3., 4), fbm(k * 1.2 + 19., 4), 0.) - vec3(.47, .47, 0.);
    float n = fbm(k * 1.25 + w * .55, 7), puff = fbm(k * 3.1 + w * .9 + 40., 6), low = fbm(k * .62 + 60., 3);
    float hot = 0., warm = 0.;
    if (i == 1) {                    // the bright heaps of the one we see best
      vec2 u = q + w.xy * .34 + (puff - .47) * .30 + (vec2(n3(k * 9.), n3(k * 9. + 7.)) - .5) * .035;
      hot = 1.00 * heap(u, px(355., 250.), vec2(.15, .17)) + .90 * heap(u, px(440., 252.), vec2(.20, .17)) + .75 * heap(u, px(545., 262.), vec2(.14, .22)) + .30 * heap(u, px(190., 235.), vec2(.42, .30)) +
            .95 * heap(u, px(275., 72.), vec2(.16, .24)) + .75 * heap(u, px(462., 108.), vec2(.09, .24)) + .85 * heap(u, px(578., 36.), vec2(.15, .15)) + .22 * heap(u, px(60., 150.), vec2(.4, .7));
      warm = 1.1 * heap(u, px(290., 75.), vec2(.33, .35)) + .8 * heap(u, px(380., 130.), vec2(.20, .34)) + .5 * heap(u, px(110., 230.), vec2(.45, .55));
    }
    warm += (i == 0 ? 0. : 1.1) * heap(p, vec2(-.62, .80), vec2(.55, .60)) * smoothstep(4.5, 7., t);
    float gone = smoothstep(-1.6, 2.2, open + float(i) * .12);
    float d = smoothstep(.26, .70, n + .22 * hot + .06 - .60 * gone);
    float a = d * (i == 0 ? .22 : i == 1 ? .66 : i == 2 ? .70 : .85);
    if (i == 0) a *= smoothstep(.06, .30, z);
    a = max(a, (i > 1 ? .55 : .12) * (1. - gone));
    float lit = smoothstep(.36, .70, n * .62 + puff * .38 + .16 * hot + .05 * warm);
    vec3 dark = mix(vec3(.105, .062, .150), vec3(.165, .078, .165), smoothstep(.35, .6, low)), pink = mix(vec3(.62, .245, .40), vec3(.44, .26, .58), smoothstep(.47, .60, low));
    vec3 c = mix(dark, pink, lit * .62);
    c = mix(c, vec3(.80, .27, .19), clamp(warm * (.25 + 1.5 * smoothstep(.34, .60, puff)) * .8 + smoothstep(.56, .72, fbm(k * .9 + 90., 4)) * .4, 0., .85) * (.15 + .75 * lit));
    float glow = hot * (.30 + 1.0 * smoothstep(.34, .64, puff));       // lit from inside: rose around, nearly white in the middle
    c = mix(c, mix(vec3(1.05, .38, .55), vec3(.80, .46, 1.0), smoothstep(.47, .60, low)), clamp(glow * 1.25, 0., .9));
    c = mix(c, vec3(1.75, 1.22, 1.50), smoothstep(.34, .88, glow) * .9);
    c *= (i == 0 ? .75 : i == 1 ? 1. : i == 2 ? .85 : .7) * (1. - .68 * smoothstep(4.6, 7.4, t));
    sum += T * a * c;
    T *= 1. - a;
  }
  sum = mix(vec3(dot(sum, vec3(.3, .5, .2))), sum, .90 - .32 * smoothstep(5., 7.5, t));    // greyer as they thin out
  sum *= mix(vec3(1.34, 1.20, 1.22), vec3(1.03, 1., .98), smoothstep(1.3, 4.6, t));       // brightest at the start
  return vec4(sum, 1. - T);
}
vec3 backdrop(vec2 p, vec3 dir) {
  vec4 w = wide_layer();
  w.a = min(w.a, 1.);
  float reach = (84. + 1.36 * (u_progress - 7.6)) / 1739.4;         // the Device's radius over its distance
  float r = acos(clamp(dot(dir, normalize(u_sun)), -1., 1.)) / reach;
  float mist = .085 * exp(-max(r - 1., 0.) * 1.0) + .036 * exp(-max(r - 1., 0.) * .28) + .008;
  mist *= .86 + .28 * fbm(vec3(p * 1.2, 7. + u_progress * .01), 4);
  mist *= smoothstep(4.5, 9., u_progress);
  mist += (h1(vec3(gl_FragCoord.xy, 3.)) - .5) * .0016;   // (too smooth for 8 bits)
  vec3 grey = vec3(1.02, 1., .97) * max(mist, 0.);
  cover = w.a + (1. - w.a) * clamp(mist * 2.2, 0., 1.);
  cover = max(cover, smoothstep(1.01, .98, r) * smoothstep(5., 6.5, u_progress));  // no stars through the Device
  return w.rgb + (1. - w.a) * grey;
}
