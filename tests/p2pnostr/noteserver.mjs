// A small note server on loopback for websockettest: node noteserver.mjs <test program>.
// The path of the address picks how it misbehaves. It exits with the result of the test program.

import crypto from 'node:crypto';
import net from 'node:net';
import { spawn } from 'node:child_process';

let badRequest = false;


function frame(opcode, data, isLast = true) {
	const body = Buffer.from(data);
	const head = body.length < 126 ? Buffer.from([0, body.length])
		: body.length < 65536 ? Buffer.from([0, 126, body.length >> 8, body.length & 255])
		: Buffer.concat([Buffer.from([0, 127]), Buffer.from(body.length.toString(16).padStart(16, '0'), 'hex')]);
	head[0] = opcode | (isLast ? 128 : 0);
	return Buffer.concat([head, body]);
}


function sendText(socket, text, path) {
	if (path === '/parts') {
		socket.write(Buffer.concat([frame(1, text.slice(0, 10), false), frame(9, 'ping'), frame(0, text.slice(10, 700), false), frame(0, text.slice(700))]));
	} else {
		socket.write(frame(1, text));
	}
}


function onText(socket, state, path, text) {
	const message = JSON.parse(text);
	if (message[0] === 'REQ') {
		state.subscriptions.set(message[1], message[2]);
		sendText(socket, JSON.stringify(['EOSE', message[1]]), path);
	} else if (message[0] === 'CLOSE') {
		state.subscriptions.delete(message[1]);
	} else if (message[0] === 'EVENT') {
		if (path === '/vanish') return socket.destroy();
		if (path === '/goodbye') return socket.write(frame(8, ''));
		if (path === '/big') socket.write(Buffer.concat([frame(1, 'x'.repeat(200000)), frame(2, 'binary')]));
		const event = message[1];
		sendText(socket, JSON.stringify(['OK', event.id, true, '']), path);
		for (const [other, { subscriptions }] of servers.get(path)) {
			for (const [name, filter] of subscriptions) {
				if (filter.kinds.includes(event.kind) && filter['#x'].includes(event.tags[0][1])) sendText(other, JSON.stringify(['EVENT', name, event]), path);
			}
		}
	} else if (message[0] === 'FLOOD') {
		for (let index = 0; index < message[1]; index++) {
			sendText(socket, JSON.stringify([index, 'x'.repeat(1000)]), path);
		}
	}
}


const servers = new Map();

const server = net.createServer((socket) => {
	const state = { subscriptions: new Map() };
	let path = '';
	let data = Buffer.alloc(0);
	socket.on('error', () => {});
	socket.on('close', () => servers.get(path)?.delete(socket));
	socket.on('data', (chunk) => {
		data = Buffer.concat([data, chunk]);
		if (path === '') {
			const end = data.indexOf('\r\n\r\n');
			if (end < 0) return;
			const head = data.subarray(0, end).toString();
			data = data.subarray(end + 4);
			path = head.split(' ')[1];
			if (/^(cookie|authorization|user-agent|origin):/im.test(head)) badRequest = true;
			if (path === '/silent') return;
			if (path === '/refuse') return socket.end('HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\n\r\n');
			if (path === '/redirect') return socket.end(`HTTP/1.1 302 Found\r\nLocation: http://127.0.0.1:${server.address().port}/plain\r\nContent-Length: 0\r\n\r\n`);
			const key = /^sec-websocket-key: *(\S+)/im.exec(head)?.[1] ?? '';
			let accept = crypto.createHash('sha1').update(`${key}258EAFA5-E914-47DA-95CA-C5AB0DC85B11`).digest('base64');
			if (path === '/wrongkey') accept = `AAAA${accept.slice(4)}`;
			const date = path === '/nodate' ? '' : `Date: ${new Date().toUTCString()}\r\n`;
			socket.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n${date}Sec-WebSocket-Accept: ${accept}\r\n\r\n`);
			if (!servers.has(path)) servers.set(path, new Map());
			servers.get(path).set(socket, state);
		}
		while (data.length >= 6) {
			let size = data[1] & 127;
			let at = 2;
			if (size === 126) {
				size = data.readUInt16BE(2);
				at = 4;
			}
			if (data.length < at + 4 + size) return;
			const mask = data.subarray(at, at + 4);
			const body = Buffer.from(data.subarray(at + 4, at + 4 + size)).map((byte, index) => byte ^ mask[index % 4]);
			const opcode = data[0] & 15;
			data = data.subarray(at + 4 + size);
			if (opcode === 1) onText(socket, state, path, body.toString());
			if (opcode === 8) socket.end();
		}
	});
});

server.listen(0, '127.0.0.1', () => {
	const child = spawn(process.argv[2], [String(server.address().port)], { stdio: 'inherit' });
	child.on('exit', (code) => {
		if (badRequest) console.log('The request said more about the player than it should. FAILED');
		process.exit(badRequest ? 1 : code ?? 1);
	});
});
