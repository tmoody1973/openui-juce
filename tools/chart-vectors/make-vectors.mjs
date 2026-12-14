// Generates tests/render_tests/charts/d3-vectors.json from d3 itself (d3-scale 4.0.3, d3-shape 3.2.1, d3-array 3.2.5).
// Usage: node tools/chart-vectors/make-vectors.mjs <path-to-node_modules> [out.json]
// node_modules is an argument because a git worktree has none; use tools/export-library/node_modules of the main checkout.
// Non-finite numbers are written as the strings "NaN", "Infinity", "-Infinity"; a null point in a line is JSON null.
import { writeFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { resolve } from 'node:path';

const nm = resolve (process.argv[2] ?? '');
const out = process.argv[3] ?? 'tests/render_tests/charts/d3-vectors.json';
if (! process.argv[2]) { console.error ('usage: make-vectors.mjs <node_modules> [out.json]'); process.exit (2); }
const load = (p) => import (pathToFileURL (`${nm}/${p}`).href);
const S = await load ('d3-scale/dist/d3-scale.mjs');
const H = await load ('d3-shape/dist/d3-shape.mjs');
const { ticks } = await load ('d3-array/dist/d3-array.mjs');

// ---- linear
const domains = [[0, 1], [0, 97], [-3.7, 12.2], [-1000, -3], [0.0013, 0.0087], [100, 0], [-5, 5], [7, 7], [0, 0]];
const ranges = [[0, 300], [250, 10], [0, 1]];
const xs = [-2000, -5, -0.5, 0, 0.3, 1, 7, 50, 97, 150, 5000];
const linear = [];
for (const d of domains) for (const r of ranges) {
  const s = S.scaleLinear ().domain (d).range (r);
  const c = { domain: d, range: r, xs, values: xs.map (x => s (x)), inverts: xs.map (y => s.invert (y)),
              ticks: {}, nice: {} };
  for (let n = 1; n <= 12; ++n) c.ticks[n] = s.ticks (n);
  for (let n = 2; n <= 12; ++n) {   // zero span included: d3's nice() must be ported as-is there too
    const nz = S.scaleLinear ().domain (d).range (r).nice (n);
    c.nice[n] = { domain: nz.domain (), ticks: nz.ticks (n), values: xs.map (x => nz (x)) };
  }
  linear.push (c);
}
const rawTicks = [];
for (const [a, b] of [[0, 1], [0, 10], [3, 3], [0.1, 0.9], [-7.3, 41], [9, -9], [1e-7, 3e-7], [0, 1e9]])
  for (const n of [0, 1, 2, 5, 10]) rawTicks.push ({ start: a, stop: b, count: n, ticks: ticks (a, b, n) });

// ---- band and point (design 6.5: bar band padding inner 0.2, outer 0.1; line point scale padding 0.5)
const band = [], point = [];
for (const n of [1, 2, 7, 13]) {
  const dom = Array.from ({ length: n }, (_, i) => i);
  for (const [pi, po, al] of [[0.2, 0.1, 0.5], [0, 0, 0.5], [0.5, 0.5, 0], [0.3, 0.1, 1]]) for (const r of [[0, 300], [300, 0]]) {
    const s = S.scaleBand ().domain (dom).range (r).paddingInner (pi).paddingOuter (po).align (al);
    band.push ({ n, paddingInner: pi, paddingOuter: po, align: al, range: r, bandwidth: s.bandwidth (), step: s.step (), values: dom.map (i => s (i)) });
  }
  for (const [pad, al] of [[0.5, 0.5], [0, 0.5], [0.25, 0]]) {
    const s = S.scalePoint ().domain (dom).range ([0, 300]).padding (pad).align (al);
    point.push ({ n, padding: pad, align: al, range: [0, 300], step: s.step (), values: dom.map (i => s (i)) });
  }
}

// ---- lines (null point breaks the line)
const curves = { linear: H.curveLinear, monotoneX: H.curveMonotoneX, step: H.curveStep };
const sets = {
  plain: [[0, 10], [10, 40], [20, 25], [30, 60], [40, 5], [50, 5], [60, 30]],
  gap: [[0, 10], [10, 40], [20, 25], null, [40, 5], [50, 5], [60, 30]],
  gapEdges: [null, [0, 10], [10, 40], [20, 25], null, null, [50, 5], [60, 30], null],
  lone: [[25, 25]],
  loneAfterGap: [[0, 10], [10, 40], null, [30, 5], null, [50, 5], [60, 30]],
  two: [[0, 10], [30, 50]],
  steep: [[0, 0], [1, 100], [2, 0], [30, 80], [31, 20]],
  coincident: [[0, 10], [10, 40], [10, 40], [20, 25], [30, 60]],
  descendingX: [[60, 10], [40, 40], [20, 25], [0, 60]],
};
const lines = [];
for (const [cn, cv] of Object.entries (curves)) for (const [sn, pts] of Object.entries (sets)) {
  const svg = H.line ().curve (cv).digits (null).defined (p => p !== null) (pts);
  lines.push ({ curve: cn, name: sn, points: pts, svg });
}

// ---- arcs. Small radii (<= 30) are also compared through parseSVGPath; chart radii (100 to 150) only through the recorded
// d3 context calls ("ops"), because parseSVGPath approximates arcs with cubics that drift by about 0.04 px at r=150.
const deg = Math.PI / 180, tau = 2 * Math.PI;
const arcSpecs = [
  { name: 'donut', innerRadius: 15, outerRadius: 30, startAngle: 0, endAngle: tau, padAngle: 0, cornerRadius: 0 },
  { name: 'disc', innerRadius: 0, outerRadius: 30, startAngle: 0, endAngle: tau, padAngle: 0, cornerRadius: 0 },
  { name: 'sector', innerRadius: 0, outerRadius: 30, startAngle: 0.3, endAngle: 1.7, padAngle: 0.5 * deg, cornerRadius: 10 },
  { name: 'annular', innerRadius: 15, outerRadius: 30, startAngle: 1, endAngle: 2.5, padAngle: 0.5 * deg, cornerRadius: 10 },
  { name: 'annularNoCorner', innerRadius: 15, outerRadius: 30, startAngle: 1, endAngle: 2.5, padAngle: 0.5 * deg, cornerRadius: 0 },
  { name: 'big', innerRadius: 15, outerRadius: 30, startAngle: 0, endAngle: 4.5, padAngle: 0.5 * deg, cornerRadius: 10 },
  { name: 'tiny', innerRadius: 15, outerRadius: 30, startAngle: 0, endAngle: 0.05, padAngle: 0.5 * deg, cornerRadius: 10 },
  { name: 'reverse', innerRadius: 15, outerRadius: 30, startAngle: 2.5, endAngle: 1, padAngle: 0.5 * deg, cornerRadius: 10 },
  { name: 'swappedRadii', innerRadius: 30, outerRadius: 15, startAngle: 0.5, endAngle: 2, padAngle: 0, cornerRadius: 0 },
  { name: 'padCollapse', innerRadius: 15, outerRadius: 30, startAngle: 0, endAngle: 0.02, padAngle: 0.1, cornerRadius: 0 },
  { name: 'point', innerRadius: 0, outerRadius: 0, startAngle: 0, endAngle: 1, padAngle: 0, cornerRadius: 0 },
  // chart radii, with and without padAngle and cornerRadius
  { name: 'chartDonut', innerRadius: 100, outerRadius: 150, startAngle: 0, endAngle: tau, padAngle: 0, cornerRadius: 0 },
  { name: 'chartDonutPadCorner', innerRadius: 100, outerRadius: 150, startAngle: 0, endAngle: tau, padAngle: 0.5 * deg, cornerRadius: 6 },
  { name: 'chartSectorPlain', innerRadius: 100, outerRadius: 150, startAngle: 0.3, endAngle: 1.7, padAngle: 0, cornerRadius: 0 },
  { name: 'chartSectorPad', innerRadius: 100, outerRadius: 150, startAngle: 0.3, endAngle: 1.7, padAngle: 0.5 * deg, cornerRadius: 0 },
  { name: 'chartSectorCorner', innerRadius: 100, outerRadius: 150, startAngle: 0.3, endAngle: 1.7, padAngle: 0, cornerRadius: 6 },
  { name: 'chartSectorPadCorner', innerRadius: 100, outerRadius: 150, startAngle: 0.3, endAngle: 1.7, padAngle: 0.5 * deg, cornerRadius: 6 },
  { name: 'chartInner60', innerRadius: 60, outerRadius: 100, startAngle: 2, endAngle: 3.6, padAngle: 0.02, cornerRadius: 4 },
  { name: 'chartPie', innerRadius: 0, outerRadius: 150, startAngle: 0, endAngle: 2.2, padAngle: 0.5 * deg, cornerRadius: 6 },
  { name: 'chartBig', innerRadius: 100, outerRadius: 150, startAngle: 0, endAngle: 4.5, padAngle: 0.5 * deg, cornerRadius: 6 },
  { name: 'chartTiny', innerRadius: 100, outerRadius: 150, startAngle: 0, endAngle: 0.05, padAngle: 0.5 * deg, cornerRadius: 6 },
  { name: 'chartReverse', innerRadius: 100, outerRadius: 150, startAngle: 2.5, endAngle: 1, padAngle: 0.5 * deg, cornerRadius: 6 },
];

// ---- pie (default: sorted descending, start at 12 o'clock, data order out)
const pieInputs = [
  { name: 'mixed', values: [3, 1, 4, 1, 5, 9, 2, 6], padAngle: 0, startAngle: 0, endAngle: tau },
  { name: 'padded', values: [3, 1, 4, 1, 5, 9, 2, 6], padAngle: 0.5 * deg, startAngle: 0, endAngle: tau },
  { name: 'allZero', values: [0, 0, 0], padAngle: 0, startAngle: 0, endAngle: tau },
  { name: 'allZeroPadded', values: [0, 0, 0], padAngle: 0.5 * deg, startAngle: 0, endAngle: tau },
  { name: 'withZero', values: [5, 0, 2.5, 0, 1], padAngle: 0.5 * deg, startAngle: 0, endAngle: tau },
  { name: 'single', values: [7], padAngle: 0.5 * deg, startAngle: 0, endAngle: tau },
  { name: 'empty', values: [], padAngle: 0, startAngle: 0, endAngle: tau },
  { name: 'halfRing', values: [1, 2, 3], padAngle: 0.02, startAngle: -Math.PI / 2, endAngle: Math.PI / 2 },
];
const pies = pieInputs.map (p => ({ ...p,
  arcs: H.pie ().startAngle (p.startAngle).endAngle (p.endAngle).padAngle (p.padAngle) (p.values)
         .map (a => ({ startAngle: a.startAngle, endAngle: a.endAngle, padAngle: a.padAngle })) }));

// Slices of two pies drawn as chart-radius arcs: the pie to arc pipeline a donut chart really uses.
for (const pname of ['padded', 'withZero'])
  pies.find (p => p.name === pname).arcs.forEach ((a, i) =>
    arcSpecs.push ({ name: `pie:${pname}#${i}`, innerRadius: 100, outerRadius: 150, cornerRadius: 6, ...a }));

// Records d3's drawing calls so the test can rebuild the exact geometry itself (see ScaleShapeTests.cpp).
const recorder = () => { const ops = [];
  return { ops, moveTo: (x, y) => ops.push (['M', x, y]), lineTo: (x, y) => ops.push (['L', x, y]),
           arc: (x, y, r, a0, a1, ccw) => ops.push (['A', x, y, r, a0, a1, ccw ? 1 : 0]), closePath: () => ops.push (['Z']) }; };
const arcGen = H.arc ().digits (null).cornerRadius (d => d.cornerRadius);   // cornerRadius is not read from the datum by default
const arcs = arcSpecs.map (a => { const r = recorder (); H.arc ().context (r).cornerRadius (d => d.cornerRadius) (a);
  return { ...a, svg: arcGen (a), ops: r.ops }; });

const json = JSON.stringify ({ versions: { 'd3-scale': '4.0.3', 'd3-shape': '3.2.1', 'd3-array': '3.2.5' },
  linear, rawTicks, band, point, lines, arcs, pies },
  (k, v) => (typeof v === 'number' && ! Number.isFinite (v)) ? String (v) : v, 1);
writeFileSync (out, json + '\n');
console.log (`wrote ${out}: ${linear.length} linear, ${band.length} band, ${point.length} point, ${lines.length} lines, ${arcs.length} arcs, ${pies.length} pies`);
