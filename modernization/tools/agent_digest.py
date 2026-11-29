"""Print a readable digest of a subagent transcript (JSON lines).

Usage: py -I agent_digest.py <transcript.jsonl> [--edits-only] [--last N]

Shows, in order, what the agent wrote as text and which files it edited or wrote (with the
start of each replacement) and which commands it ran. Use it to pick up work an agent was
stopped in the middle of, without reading the whole transcript.
"""
import io
import json
import sys


def short(text, limit):
	text = str(text).replace('\r', '')
	return text if len(text) <= limit else text[:limit] + ' ...[%d more chars]' % (len(text) - limit)


def main():
	if len(sys.argv) < 2:
		print(__doc__)
		return
	path = sys.argv[1]
	edits_only = '--edits-only' in sys.argv
	last = None
	if '--last' in sys.argv:
		last = int(sys.argv[sys.argv.index('--last') + 1])
	out = []
	for line in io.open(path, encoding='utf-8', errors='replace'):
		try:
			entry = json.loads(line)
		except ValueError:
			continue
		if entry.get('type') != 'assistant':
			continue
		message = entry.get('message')
		if not isinstance(message, dict):
			continue
		content = message.get('content')
		if not isinstance(content, list):
			continue
		for block in content:
			kind = block.get('type')
			if kind == 'text' and not edits_only:
				text = block.get('text', '').strip()
				if text:
					out.append('SAID: ' + short(text, 1500))
			elif kind == 'tool_use':
				name = block.get('name', '')
				args = block.get('input', {}) or {}
				if name == 'Edit':
					out.append('EDIT %s\n   old: %s\n   new: %s' % (args.get('file_path'), short(args.get('old_string', ''), 240), short(args.get('new_string', ''), 500)))
				elif name == 'Write':
					out.append('WRITE %s (%d chars)' % (args.get('file_path'), len(str(args.get('content', '')))))
				elif name in ('Bash', 'PowerShell') and not edits_only:
					out.append('RAN: ' + short(args.get('command', ''), 300))
	if last is not None:
		out = out[-last:]
	sys.stdout.reconfigure(encoding='utf-8', errors='replace')
	print('\n'.join(out))


if __name__ == '__main__':
	main()
