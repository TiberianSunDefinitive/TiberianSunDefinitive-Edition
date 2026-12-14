// Writes code/achicons.h, the achievement badge glyph table, from the owner's accepted achievement glyph set
// (owner_set.json of the ach-icons job, queue/w2/achicons-2541.md). A change to one glyph is a change to that file and
// a run of this script; nothing else in the engine names a point.
//
//   node tools/ach_icons/make_ach_icons.js <owner_set.json> [<out achicons.h>] [--use NAME=letter ...]
//
// --use FACTORY=b takes the glyph's listed alternative b instead of its chosen drawing, so the owner's pick among the
// candidates is a data change. Deterministic: the same input gives the same bytes. Elements are kept in paint order: a
// polygon becomes its points, a circle or ellipse its centre and radii, and a path (absolute M, L, A and Z only) a
// polygon with each arc flattened to segments of at most 7.5 degrees. Any other element kind or path command is an
// error, so that a new kind in the set is noticed and taught to the engine rather than dropped.
//
// Kept apart from tools/hud_icons and code/hudicons.h (the HUD lane's table) so the two branches merge without
// conflict; both describe the same 48-unit filled shapes and could later share one table format and drawing routine.

'use strict';
const fs = require('fs');
const path = require('path');

// Every glyph name the achievement catalog uses, and LOCK for sealed entries.
const NAMES = [
	'STAR', 'MEDAL', 'CHEVRON', 'TARGET', 'SHIELD', 'BOLT', 'GLOBE', 'RADAR', 'SKULL', 'BIOHAZARD', 'TANK', 'FACTORY',
	'HELMET', 'TACITUS', 'FLAME', 'CRATE', 'EMP', 'LOCK',
];
const ARC_STEP = Math.PI / 24;

function fail(message) {
	process.stderr.write('make_ach_icons: ' + message + '\n');
	process.exit(1);
}

const positional = [];
const use = {};
for (let i = 2; i < process.argv.length; i++) {
	const arg = process.argv[i];
	if (arg === '--use') {
		const pick = (process.argv[++i] || '').match(/^([A-Z_]+)=([a-z])$/);
		if (!pick) fail('--use takes NAME=letter');
		use[pick[1]] = pick[2];
	} else {
		positional.push(arg);
	}
}
const input = positional[0];
if (!input) fail('usage: node make_ach_icons.js <owner_set.json> [<out>] [--use NAME=letter]');
const output = positional[1] || path.join(__dirname, '..', '..', 'code', 'achicons.h');
const set = JSON.parse(fs.readFileSync(input, 'utf8'));
if (!set.ids) fail('no "ids" in ' + input);
if (set.medal !== 'plate' || !set.plate || typeof set.plate.chamfer_of_r !== 'number') fail('the set names no plate medal');

for (const id of Object.keys(set.ids)) {
	if (!NAMES.includes(id)) fail('id ' + id + ' is not one the engine knows');
}
for (const id of NAMES) {
	if (!set.ids[id]) fail('id ' + id + ' is missing from the set');
}

const check = (n) => {
	if (!Number.isFinite(n) || n < 0 || n > 48) fail('coordinate ' + n + ' outside the 48 unit box');
	return n;
};
const num = (n) => {
	const r = Math.round(n * 1000) / 1000;
	const s = Number.isInteger(r) ? r.toFixed(1) : String(r);
	return (s === '-0.0' ? '0.0' : s) + 'f';
};

// The points of an SVG elliptical arc (no rotation) from (x1, y1) to (x2, y2), the start left out.
function arc_points(x1, y1, rx, ry, large, sweep, x2, y2) {
	if (rx <= 0 || ry <= 0) return [[x2, y2]];
	const dx = (x1 - x2) / 2;
	const dy = (y1 - y2) / 2;
	const lambda = (dx * dx) / (rx * rx) + (dy * dy) / (ry * ry);
	if (lambda > 1) {
		rx *= Math.sqrt(lambda);
		ry *= Math.sqrt(lambda);
	}
	const num2 = rx * rx * ry * ry - rx * rx * dy * dy - ry * ry * dx * dx;
	const den = rx * rx * dy * dy + ry * ry * dx * dx;
	let k = Math.sqrt(Math.max(0, num2 / den));
	if (large === sweep) k = -k;
	const cxp = k * (rx * dy) / ry;
	const cyp = k * -(ry * dx) / rx;
	const cx = cxp + (x1 + x2) / 2;
	const cy = cyp + (y1 + y2) / 2;
	const angle = (ux, uy, vx, vy) => {
		const a = Math.atan2(ux * vy - uy * vx, ux * vx + uy * vy);
		return a;
	};
	const t1 = angle(1, 0, (dx - cxp) / rx, (dy - cyp) / ry);
	let dt = angle((dx - cxp) / rx, (dy - cyp) / ry, (-dx - cxp) / rx, (-dy - cyp) / ry);
	if (!sweep && dt > 0) dt -= 2 * Math.PI;
	if (sweep && dt < 0) dt += 2 * Math.PI;
	const steps = Math.max(1, Math.ceil(Math.abs(dt) / ARC_STEP));
	const out = [];
	for (let s = 1; s < steps; s++) {
		const t = t1 + dt * s / steps;
		out.push([cx + rx * Math.cos(t), cy + ry * Math.sin(t)]);
	}
	out.push([x2, y2]);
	return out;
}

function path_points(id, d) {
	const tokens = d.trim().split(/[\s,]+|(?=[A-Za-z])|(?<=[A-Za-z])/).filter((t) => t !== '');
	const pts = [];
	let at = 0;
	const next = () => {
		const v = Number(tokens[at++]);
		if (!Number.isFinite(v)) fail(id + ': bad number in path');
		return v;
	};
	let closed = false;
	while (at < tokens.length) {
		const cmd = tokens[at++];
		if (cmd === 'M') {
			if (pts.length) fail(id + ': a path may hold one figure only');
			pts.push([next(), next()]);
		} else if (cmd === 'L') {
			pts.push([next(), next()]);
		} else if (cmd === 'A') {
			const rx = next(), ry = next(), rot = next(), large = next(), sweep = next(), x = next(), y = next();
			if (rot !== 0) fail(id + ': a rotated arc is not supported');
			const [x1, y1] = pts[pts.length - 1];
			for (const p of arc_points(x1, y1, rx, ry, large !== 0, sweep !== 0, x, y)) pts.push(p);
		} else if (cmd === 'Z') {
			closed = true;
		} else {
			fail(id + ': path command "' + cmd + '" is not drawn by the engine');
		}
	}
	if (!closed) fail(id + ': a path must be closed with Z');
	const clean = [];
	for (const p of pts) {
		const last = clean[clean.length - 1];
		if (!last || Math.abs(last[0] - p[0]) > 1e-6 || Math.abs(last[1] - p[1]) > 1e-6) clean.push(p);
	}
	const first = clean[0];
	const last = clean[clean.length - 1];
	if (clean.length > 1 && Math.abs(last[0] - first[0]) < 1e-6 && Math.abs(last[1] - first[1]) < 1e-6) clean.pop();
	return clean;
}

const points = [];
const elements = [];
const glyphs = [];
let most = 0;
for (const id of NAMES) {
	const glyph = set.ids[id];
	let list = glyph.elements;
	let picked = glyph.column || '';
	if (use[id]) {
		if (!glyph.alternatives || Array.isArray(glyph.alternatives) || !glyph.alternatives[use[id]]) {
			fail(id + ': no drawn alternative ' + use[id]);
		}
		list = glyph.alternatives[use[id]];
		picked = use[id];
	}
	const first = elements.length;
	for (const e of list) {
		const cut = e.cut === true ? 1 : 0;
		if (e.t === 'polygon' || e.t === 'path') {
			let xy;
			if (e.t === 'polygon') {
				const raw = e.points.trim().split(/[\s,]+/).map(Number);
				if (raw.length < 6 || (raw.length & 1)) fail(id + ': a polygon needs three points or more');
				xy = [];
				for (let i = 0; i < raw.length; i += 2) xy.push([raw[i], raw[i + 1]]);
			} else {
				xy = path_points(id, e.d);
				if (xy.length < 3) fail(id + ': a path needs three points or more');
			}
			most = Math.max(most, xy.length);
			elements.push({kind: 'ACH_ICON_POLYGON', cut, start: points.length / 2, count: xy.length});
			for (const [x, y] of xy) points.push(check(x), check(y));
		} else if (e.t === 'circle' || e.t === 'ellipse') {
			const rx = e.t === 'circle' ? e.r : e.rx;
			const ry = e.t === 'circle' ? e.r : e.ry;
			if (!(rx > 0 && ry > 0)) fail(id + ': a circle or ellipse needs radii');
			check(e.cx - rx); check(e.cx + rx); check(e.cy - ry); check(e.cy + ry);
			elements.push({kind: 'ACH_ICON_ELLIPSE', cut, start: points.length / 2, count: 2});
			points.push(e.cx, e.cy, rx, ry);
		} else {
			fail(id + ': element kind "' + e.t + '" is not drawn by the engine');
		}
	}
	if (elements.length === first) fail(id + ': no elements');
	glyphs.push({id, first, count: elements.length - first, note: picked + (glyph.pending_owner_look ? ' (pending the owner\'s look)' : '') + ' ' + (glyph.from || '')});
}

let out = '';
out += '/*******************************************************************************\n';
out += ' *                                O P E N  T S\n';
out += ' *******************************************************************************\n';
out += ' * SPDX-License-Identifier: GPL-3.0-or-later\n';
out += ' * Copyright 2026 OpenTS contributors\n';
out += ' *\n';
out += ' * See LICENSE.md for applicable additional terms and warranty disclaimers.\n';
out += ' ******************************************************************************/\n\n';
out += '// GENERATED by tools/ach_icons/make_ach_icons.js from the accepted achievement glyph set (owner_set.json). Do not\n';
out += '// edit: change the set and run the script again. Each glyph is a list of filled elements in a 48 x 48 box, y down, in\n';
out += '// paint order. An element marked Cut is painted in the colour of the plate behind the glyph, over what is drawn.\n';
out += '// An ellipse element holds its centre and radii as two points: (cx, cy), (rx, ry). Arcs are already flattened.\n';
out += '// Pure data, no engine types.\n\n';
out += '#pragma once\n\n';
out += 'enum AchIconElementKind : unsigned char {\n\tACH_ICON_POLYGON,\n\tACH_ICON_ELLIPSE\n};\n\n';
out += 'struct AchIconElement {\n\tunsigned char Kind;\n\tunsigned char Cut;\n\tunsigned short Start;\t// first point in AchIconPoints\n\tunsigned short Count;\t// points\n};\n\n';
out += 'struct AchIconEntry {\n\tchar const * Name;\n\tunsigned short First;\t// first element in AchIconElements\n\tunsigned short Count;\t// elements\n};\n\n';
out += '// The medal is a plate: the 2r square of the badge with each corner cut at 45 degrees by this share of r.\n';
out += 'float const ACH_PLATE_CHAMFER = ' + num(set.plate.chamfer_of_r) + ';\n\n';
out += 'int const ACH_ICON_COUNT = ' + glyphs.length + ';\n';
out += 'int const ACH_ICON_POINTS = ' + (points.length / 2) + ';\n';
out += 'int const ACH_ICON_ELEMENTS = ' + elements.length + ';\n';
out += 'int const ACH_ICON_MOST_POINTS = ' + most + ';\t// the most points of one polygon\n\n';
out += 'inline float const AchIconPoints[ACH_ICON_POINTS * 2] = {\n';
const written = points.map(num);
for (let i = 0; i < written.length; i += 8) {
	out += '\t' + written.slice(i, i + 8).join(', ') + ',\n';
}
out += '};\n\n';
out += 'inline AchIconElement const AchIconElements[ACH_ICON_ELEMENTS] = {\n';
for (const e of elements) {
	out += '\t{' + e.kind + ', ' + e.cut + ', ' + e.start + ', ' + e.count + '},\n';
}
out += '};\n\n';
out += '// By the Glyph= names of ACHIEVEMENTS.INI; LOCK is the sealed badge.\n';
out += 'inline AchIconEntry const AchIcons[ACH_ICON_COUNT] = {\n';
for (const g of glyphs) {
	out += '\t{"' + g.id + '", ' + g.first + ', ' + g.count + '},\t// ' + g.note.trim() + '\n';
}
out += '};\n';

fs.writeFileSync(output, out.replace(/\n/g, '\r\n'));
process.stdout.write('make_ach_icons: ' + glyphs.length + ' glyphs, ' + elements.length + ' elements, ' + (points.length / 2) +
	' points' + (Object.keys(use).length ? ' (' + Object.entries(use).map(([k, v]) => k + '=' + v).join(', ') + ')' : '') + ' -> ' + output + '\n');
