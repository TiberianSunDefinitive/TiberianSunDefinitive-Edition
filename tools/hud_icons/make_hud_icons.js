// Writes code/hudicons.h, the HUD's icon table, from the owner's accepted icon set (owner_set.json of the
// hud-icons job, queue/w2/hudrefresh-2530.md H1) and, after it, the accepted weather set (weather_set.json,
// queue/w2/hudrefresh-2530-r3.md H8). A change to one icon is a change to those files and a run of this script;
// nothing else in the engine names a point.
//
//   node tools/hud_icons/make_hud_icons.js <owner_set.json> [<weather_set.json>] [<out hudicons.h>]
//
// Deterministic: the same input gives the same bytes. Elements are kept in paint order; a polygon becomes its
// points, a circle its centre and radius, and a path (absolute M, L, A, Z: the weather set's arcs) a polygon whose
// arcs are flattened here at a fixed step. Any other element kind or path command is an error, so that a new kind in
// a set is noticed and taught to the engine rather than dropped. Without the weather set the output is exactly the
// 34-icon table of round one; with it the 34 come out the same and the 13 weather icons follow, each section of the
// point list on its own lines.

'use strict';
const fs = require('fs');
const path = require('path');

// The engine's order (HudGlyphType in code/hud.cpp), then the four build tab pictograms.
const ORDER = [
	'REPAIR', 'SELL', 'POWER', 'WAY', 'GEAR', 'BARRACKS', 'TURRET', 'INF', 'TANK', 'UP', 'DOWN', 'GDI', 'NOD',
	'FLAGS', 'CHAT', 'GUARD', 'STOP', 'SCATTER', 'DEPLOY', 'GROUP', 'BEACON', 'TAUNT', 'ATTACKMOVE', 'HOLDGROUND',
	'REVERSE', 'EYE', 'SCOUT', 'PRONE', 'AGGRESSIVE', 'HOLDFIRE',
	'TAB_STRUCTURES', 'TAB_DEFENCES', 'TAB_INFANTRY', 'TAB_VEHICLES',
];

// The weather icons, in the order of WeatherWord::Word (weatherword.h) from WORD_CLEAR, WX_EVENT for WORD_EVENT.
const WEATHER_ORDER = [
	'WX_CLEAR', 'WX_OVERCAST', 'WX_LIGHT_RAIN', 'WX_HEAVY_RAIN', 'WX_SNOW', 'WX_HEAVY_SNOW', 'WX_THUNDERSTORM',
	'WX_ION_STORM', 'WX_DUST_STORM', 'WX_BLIZZARD', 'WX_FOG', 'WX_SPORES', 'WX_EVENT',
];

// An arc is cut into segments of at most this angle.
const ARC_STEP = Math.PI / 12;

function fail(message) {
	process.stderr.write('make_hud_icons: ' + message + '\n');
	process.exit(1);
}

const args = process.argv.slice(2);
const input = args[0];
if (!input) fail('usage: node make_hud_icons.js <owner_set.json> [<weather_set.json>] [<out>]');
let weatherInput = '';
let output = path.join(__dirname, '..', '..', 'code', 'hudicons.h');
for (const arg of args.slice(1)) {
	if (/\.json$/i.test(arg)) weatherInput = arg;
	else output = arg;
}

function load(file, order) {
	const set = JSON.parse(fs.readFileSync(file, 'utf8'));
	if (!set.ids) fail('no "ids" in ' + file);
	for (const id of Object.keys(set.ids)) {
		if (!order.includes(id)) fail('id ' + id + ' is not one the engine knows');
	}
	for (const id of order) {
		if (!set.ids[id]) fail('id ' + id + ' is missing from ' + file);
	}
	if (set.pending_owner_look === true) fail(file + ' is still pending the owner\'s look');
	return(set);
}

const set = load(input, ORDER);
const weather = weatherInput ? load(weatherInput, WEATHER_ORDER) : null;

const num = (v) => {
	const n = Number(v);
	if (!Number.isFinite(n) || n < 0 || n > 48) fail('coordinate ' + v + ' outside the 48 unit box');
	return Number.isInteger(n) ? n.toFixed(1) + 'f' : String(n) + 'f';
};

// A flattened point, rounded to 1/100 of a unit so that the output does not depend on the last bits of the maths.
const round = (v) => Math.round(v * 100) / 100;

// SVG arc (endpoint form) to points after the start, the end included (SVG 1.1 F.6.5, radii scaled up if too small).
function arc(x1, y1, rx, ry, rotation, large, sweep, x2, y2) {
	if (rx === 0 || ry === 0 || (x1 === x2 && y1 === y2)) return([[x2, y2]]);
	rx = Math.abs(rx);
	ry = Math.abs(ry);
	const phi = rotation * Math.PI / 180;
	const cos = Math.cos(phi), sin = Math.sin(phi);
	const dx = (x1 - x2) / 2, dy = (y1 - y2) / 2;
	const xp = cos * dx + sin * dy, yp = -sin * dx + cos * dy;
	const lambda = (xp * xp) / (rx * rx) + (yp * yp) / (ry * ry);
	if (lambda > 1) {
		rx *= Math.sqrt(lambda);
		ry *= Math.sqrt(lambda);
	}
	const numerator = rx * rx * ry * ry - rx * rx * yp * yp - ry * ry * xp * xp;
	const denominator = rx * rx * yp * yp + ry * ry * xp * xp;
	let factor = Math.sqrt(Math.max(0, numerator / denominator));
	if (large === sweep) factor = -factor;
	const cxp = factor * rx * yp / ry, cyp = -factor * ry * xp / rx;
	const cx = cos * cxp - sin * cyp + (x1 + x2) / 2;
	const cy = sin * cxp + cos * cyp + (y1 + y2) / 2;
	const angle = (ux, uy, vx, vy) => Math.atan2(ux * vy - uy * vx, ux * vx + uy * vy);
	const theta = angle(1, 0, (xp - cxp) / rx, (yp - cyp) / ry);
	let delta = angle((xp - cxp) / rx, (yp - cyp) / ry, (-xp - cxp) / rx, (-yp - cyp) / ry);
	if (!sweep && delta > 0) delta -= 2 * Math.PI;
	if (sweep && delta < 0) delta += 2 * Math.PI;
	const steps = Math.max(1, Math.ceil(Math.abs(delta) / ARC_STEP));
	const out = [];
	for (let step = 1; step < steps; step++) {
		const t = theta + delta * step / steps;
		const ex = rx * Math.cos(t), ey = ry * Math.sin(t);
		out.push([cos * ex - sin * ey + cx, sin * ex + cos * ey + cy]);
	}
	out.push([x2, y2]);
	return(out);
}

// A path of absolute M, L, A and one closing Z, as the points of one polygon.
function flatten(id, d) {
	const tokens = d.trim().match(/[A-Za-z]|-?\d*\.?\d+(?:e[-+]?\d+)?/g) || [];
	const points = [];
	let at = 0, command = '', x = 0, y = 0, closed = false;
	const next = () => {
		if (at >= tokens.length || /[A-Za-z]/.test(tokens[at])) fail(id + ': path "' + d + '" is short of a number');
		return(Number(tokens[at++]));
	};
	while (at < tokens.length) {
		if (/[A-Za-z]/.test(tokens[at])) command = tokens[at++];
		if (closed) fail(id + ': path "' + d + '" goes on after Z');
		if (command === 'M') {
			if (points.length) fail(id + ': path "' + d + '" has more than one M');
			x = next(); y = next();
			points.push([x, y]);
			command = 'L';
		} else if (command === 'L') {
			x = next(); y = next();
			points.push([x, y]);
		} else if (command === 'A') {
			const rx = next(), ry = next(), rotation = next(), large = next(), sweep = next(), x2 = next(), y2 = next();
			for (const p of arc(x, y, rx, ry, rotation, large !== 0, sweep !== 0, x2, y2)) points.push(p);
			x = x2; y = y2;
		} else if (command === 'Z' || command === 'z') {
			closed = true;
		} else {
			fail(id + ': path command "' + command + '" is not drawn by the engine');
		}
	}
	if (!closed) fail(id + ': path "' + d + '" is not closed');
	const last = points[points.length - 1];
	if (points.length > 1 && last[0] === points[0][0] && last[1] === points[0][1]) points.pop();
	return(points.map((p) => [round(p[0]), round(p[1])]));
}

const sections = [];
const points = [];
const elements = [];
const icons = [];
function add(source, order, file) {
	const firstPoint = points.length;
	for (const id of order) {
		const icon = source.ids[id];
		const first = elements.length;
		for (const e of icon.elements) {
			const cut = e.cut === true ? 1 : 0;
			let xy = null;
			if (e.t === 'polygon') {
				xy = e.points.trim().split(/[\s,]+/);
			} else if (e.t === 'path') {
				xy = [].concat(...flatten(id, e.d));
			} else if (e.t === 'circle') {
				elements.push({kind: 'HUD_ICON_CIRCLE', cut, start: points.length / 2, count: 2});
				points.push(num(e.cx), num(e.cy), num(e.r), '0.0f');
				continue;
			} else {
				fail(id + ': element kind "' + e.t + '" is not drawn by the engine');
			}
			if (xy.length < 6 || (xy.length & 1)) fail(id + ': a polygon needs three points or more');
			if (xy.length / 2 > 32) fail(id + ': a polygon has more than the 32 points Draw_Glyph takes');
			elements.push({kind: 'HUD_ICON_POLYGON', cut, start: points.length / 2, count: xy.length / 2});
			for (const v of xy) points.push(num(v));
		}
		icons.push({id, first, count: elements.length - first, from: icon.from || '', column: icon.column || ''});
	}
	sections.push({file, firstPoint, endPoint: points.length, firstIcon: icons.length - order.length});
}
add(set, ORDER, 'owner_set.json');
if (weather) add(weather, WEATHER_ORDER, 'weather_set.json');

let out = '';
out += '/*******************************************************************************\n';
out += ' *                                O P E N  T S\n';
out += ' *******************************************************************************\n';
out += ' * SPDX-License-Identifier: GPL-3.0-or-later\n';
out += ' * Copyright 2026 OpenTS contributors\n';
out += ' *\n';
out += ' * See LICENSE.md for applicable additional terms and warranty disclaimers.\n';
out += ' ******************************************************************************/\n\n';
if (weather) {
	out += '// GENERATED by tools/hud_icons/make_hud_icons.js from the accepted HUD icon set (owner_set.json) and the accepted\n';
	out += '// weather set (weather_set.json). Do not edit: change a set and run the script again. Each icon is a list of filled\n';
	out += '// elements in a 48 x 48 box, y down, in paint order. An element marked Cut is painted in the colour behind the icon,\n';
	out += '// over what is already drawn. A circle element holds its centre and radius as two points: (cx, cy), (r, 0); a path\n';
	out += '// of the set is a polygon here, its arcs flattened by the script. Pure data, no engine types.\n\n';
} else {
	out += '// GENERATED by tools/hud_icons/make_hud_icons.js from the accepted HUD icon set (owner_set.json). Do not edit:\n';
	out += '// change the set and run the script again. Each icon is a list of filled elements in a 48 x 48 box, y down, in\n';
	out += '// paint order. An element marked Cut is painted in the colour behind the icon, over what is already drawn.\n';
	out += '// A circle element holds its centre and radius as two points: (cx, cy), (r, 0). Pure data, no engine types.\n\n';
}
out += '#pragma once\n\n';
out += 'enum HudIconElementKind : unsigned char {\n\tHUD_ICON_POLYGON,\n\tHUD_ICON_CIRCLE\n};\n\n';
out += 'struct HudIconElement {\n\tunsigned char Kind;\n\tunsigned char Cut;\n\tunsigned short Start;\t// first point in HudIconPoints\n\tunsigned short Count;\t// points\n};\n\n';
out += 'struct HudIconEntry {\n\tchar const * Name;\n\tunsigned short First;\t// first element in HudIconElements\n\tunsigned short Count;\t// elements\n};\n\n';
out += 'int const HUD_ICON_COUNT = ' + icons.length + ';\n';
out += 'int const HUD_ICON_POINTS = ' + (points.length / 2) + ';\n';
out += 'int const HUD_ICON_ELEMENTS = ' + elements.length + ';\n';
if (weather) {
	out += 'int const HUD_ICON_WEATHER_FIRST = ' + sections[1].firstIcon + ';\t// WX_CLEAR; the weather icons follow in the order of WeatherWord::Word\n';
	out += 'int const HUD_ICON_WEATHER_COUNT = ' + WEATHER_ORDER.length + ';\n';
}
out += '\n';
out += 'inline float const HudIconPoints[HUD_ICON_POINTS * 2] = {\n';
for (let s = 0; s < sections.length; s++) {
	if (s > 0) out += '\t// ' + sections[s].file + '\n';
	for (let i = sections[s].firstPoint; i < sections[s].endPoint; i += 8) {
		out += '\t' + points.slice(i, Math.min(i + 8, sections[s].endPoint)).join(', ') + ',\n';
	}
}
out += '};\n\n';
out += 'inline HudIconElement const HudIconElements[HUD_ICON_ELEMENTS] = {\n';
for (const e of elements) {
	out += '\t{' + e.kind + ', ' + e.cut + ', ' + e.start + ', ' + e.count + '},\n';
}
out += '};\n\n';
out += weather ? '// In the order of HudGlyphType (hud.cpp), then the build tabs, then the weather icons.\n'
	: '// In the order of HudGlyphType (hud.cpp), then the build tabs.\n';
out += 'inline HudIconEntry const HudIcons[HUD_ICON_COUNT] = {\n';
for (const i of icons) {
	out += '\t{"' + i.id + '", ' + i.first + ', ' + i.count + '},\t// ' + i.column + ' ' + i.from + '\n';
}
out += '};\n';

fs.writeFileSync(output, out.replace(/\n/g, '\r\n'));
process.stdout.write('make_hud_icons: ' + icons.length + ' icons, ' + elements.length + ' elements, ' + (points.length / 2) + ' points -> ' + output + '\n');
