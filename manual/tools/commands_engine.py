"""Extract registered commands and adjudicate direct controls and launch options.

Registered ``CommandClass`` metadata comes from the exact objects added to
``AllCommands``. Direct key handlers and command-line branches are deliberately
kept behind a strict adapter: the scanner owns discovery, while the manifest
supplies the short public explanation that source syntax cannot express.
"""

from dataclasses import dataclass
from pathlib import Path
import ast
import re

import yaml

import extract_engine
import ini_inventory
import schema_validation


ROOT = Path(__file__).resolve().parents[2]
CODE = ROOT / "code"
MANIFEST = ROOT / "manual" / "data" / "command-adapters.yaml"
INIT_SOURCE = CODE / "init.cpp"
LANGUAGE_SOURCE = CODE / "language" / "language.rc"

ALL_BUILDS = ["release", "debug"]
SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl"}
DIRECT_KEY_CALLS = re.compile(
    r"\b(?:Keyboard\s*->\s*Down|GetKeyState|GetAsyncKeyState|RegisterHotKey|MapVirtualKey)"
    r"\s*\(([^;]*)\)"
)


@dataclass(frozen=True)
class Site:
    file: str
    function: str
    expression: str
    guard: str | None
    line: int
    context: str

    @property
    def identity(self):
        return (self.file, self.function, self.expression, self.guard)

    @property
    def source(self):
        return f"{self.file}:{self.line}"


def read(path):
    return Path(path).read_text(encoding="latin-1")


def matching_brace(text, opening):
    return ini_inventory._matching_brace(text, opening)


def matching_parenthesis(text, opening):
    depth = 0
    quote = None
    escaped = False
    for index in range(opening, len(text)):
        character = text[index]
        if quote is not None:
            if escaped:
                escaped = False
            elif character == "\\":
                escaped = True
            elif character == quote:
                quote = None
            continue
        if character in {"'", '"'}:
            quote = character
        elif character == "(":
            depth += 1
        elif character == ")":
            depth -= 1
            if depth == 0:
                return index
    raise ValueError("unbalanced condition parentheses")


def function_span(text, name):
    matches = [span for span in ini_inventory.function_spans(text) if span[2] == name]
    if len(matches) != 1:
        raise ValueError(f"expected one definition of {name}, found {len(matches)}")
    return matches[0]


def line_number(text, position):
    return text.count("\n", 0, position) + 1


def route_id(identifier):
    # Launch options publish under /using/command-line/, where the kind
    # prefix would be redundant in the URL.
    if identifier.startswith("launch:"):
        identifier = identifier[len("launch:"):]
    slug = re.sub(r"[^a-z0-9]+", "-", identifier.lower()).strip("-")
    if not slug:
        raise ValueError(f"cannot derive a command route from {identifier!r}")
    return slug


def _decode_rc_string(value):
    try:
        return ast.literal_eval('"' + value + '"')
    except (SyntaxError, ValueError) as error:
        raise ValueError(f"invalid language resource string {value!r}") from error


def language_strings(text=None):
    text = read(LANGUAGE_SOURCE) if text is None else text
    strings = {}
    for match in re.finditer(
            r'^\s*(TXT_[A-Z0-9_]+)\s+"((?:[^"\\]|\\.)*)"\s*$', text, re.M):
        token, value = match.groups()
        strings[token] = _decode_rc_string(value)
    return strings


def class_bodies(text):
    bodies = {}
    for match in re.finditer(
            r"\bclass\s+(\w+CommandClass)\s*:\s*public\s+CommandClass\s*\{", text):
        opening = text.find("{", match.start(), match.end())
        closing = matching_brace(text, opening)
        bodies[match.group(1)] = (text[opening + 1:closing], match.start())
    return bodies


def method_body(class_body, method):
    match = re.search(rf"\b{re.escape(method)}\s*\(\s*(?:void)?\s*\)\s*const(?:\s+override)?\s*\{{", class_body)
    if not match:
        return None
    opening = class_body.find("{", match.start(), match.end())
    closing = matching_brace(class_body, opening)
    return class_body[opening + 1:closing]


def _method_text(class_name, body, method, resources, team=None, fallback=None,
                 members=None):
    source = method_body(body, method)
    if source is None:
        if fallback is not None:
            return fallback
        raise ValueError(f"{class_name}: no supported {method}() definition")
    formatted = re.search(
        r"(?:sprintf\s*\(\s*\w+|snprintf\s*\(\s*\w+\s*,\s*[^,]+)\s*,\s*(?:"
        r'"(?P<literal>(?:[^"\\]|\\.)*)"|'
        r"Fetch_String\s*\(\s*(?P<token>TXT_[A-Z0-9_]+)\s*\))\s*,\s*(?:Team|Number)\s*\)",
        source,
    )
    if formatted:
        if team is None:
            raise ValueError(f"{class_name}.{method}: Team format without a team number")
        template = (_decode_rc_string(formatted.group("literal"))
                    if formatted.group("literal") is not None
                    else resources.get(formatted.group("token")))
        if template is None:
            raise ValueError(
                f"{class_name}.{method}: missing language token {formatted.group('token')}")
        try:
            return template % team
        except (TypeError, ValueError) as error:
            raise ValueError(f"{class_name}.{method}: unsupported format {template!r}") from error

    # A return expression can be bare or wrapped in parentheses.
    def returned(expression):
        return re.search(r"\breturn\s*(?P<outer>\()?\s*" + expression
                         + r"\s*(?(outer)\))\s*;", source)

    fetched = returned(r"Fetch_String\s*\(\s*\(?\s*(TXT_[A-Z0-9_]+)\s*\)?\s*\)")
    if fetched:
        token = fetched.group(2)
        if token not in resources:
            raise ValueError(f"{class_name}.{method}: missing language token {token}")
        return resources[token]

    literal = returned(r'"((?:[^"\\]|\\.)*)"')
    if literal:
        return _decode_rc_string(literal.group(2))
    member = returned(r"(\w+)")
    if member and members and member.group(2) in members:
        return members[member.group(2)]
    raise ValueError(f"{class_name}.{method}: unsupported metadata expression")


def _constant(token):
    if token.isdigit():
        return int(token)
    for path in sorted(CODE.rglob("*.h")):
        found = re.search(rf"\b{re.escape(token)}\s*=\s*(\d+)\s*;", read(path))
        if found:
            return int(found.group(1))
    raise ValueError(f"unsupported loop limit {token!r}")


def _split_arguments(text):
    parts, depth, current, index = [], 0, "", 0
    while index < len(text):
        char = text[index]
        if char == '"':
            end = index + 1
            while end < len(text) and text[end] != '"':
                end += 2 if text[end] == "\\" else 1
            current += text[index:end + 1]
            index = end + 1
            continue
        if char == "(":
            depth += 1
        elif char == ")":
            depth -= 1
        if char == "," and depth == 0:
            parts.append(current.strip())
            current = ""
        else:
            current += char
        index += 1
    if current.strip():
        parts.append(current.strip())
    return parts


def _call_arguments(text, start):
    """Return the text between the parenthesis at ``start`` and its partner."""

    depth, index = 0, start
    while index < len(text):
        char = text[index]
        if char == '"':
            index += 1
            while index < len(text) and text[index] != '"':
                index += 2 if text[index] == "\\" else 1
        elif char == "(":
            depth += 1
        elif char == ")":
            depth -= 1
            if depth == 0:
                return text[start + 1:index]
        index += 1
    raise ValueError("unbalanced call arguments")


def _factory_command(factory, arguments):
    """Find the class a command factory creates and the strings its constructor stores.

    Returns the class name, its body, the source path, and a map from each
    constructor member that holds a literal string, or a number formatted into
    one, to its value.
    """

    scope, _, name = factory.rpartition("::")
    definition = re.compile(
        rf"CommandClass\s+const\s*\*\s*{re.escape(name)}\s*\(([^)]*)\)\s*\{{")
    for path in sorted(CODE.rglob("*.cpp")):
        text = extract_engine.strip_comments(read(path))
        if scope:
            blocks = re.finditer(rf"\bnamespace\s+{re.escape(scope)}\s*\{{", text)
            match = next((found for block in blocks
                          if (found := definition.search(
                              text, block.end(), matching_brace(text, block.end() - 1)))), None)
        else:
            match = definition.search(text)
        if not match:
            continue
        opening = text.find("{", match.start(), match.end())
        function = text[opening + 1:matching_brace(text, opening)]
        parameters = [
            re.findall(r"\w+", parameter)[-1]
            for parameter in _split_arguments(match.group(1)) if parameter.strip()]
        values = _split_arguments(arguments)
        environment = {
            name: int(value) for name, value in zip(parameters, values) if value.isdigit()}
        created = re.search(r"\bnew\s+(\w+CommandClass)\s*(?=[(;)])", function)
        if not created:
            raise ValueError(f"{factory}: no supported command construction")
        class_name = created.group(1)
        tail = function[created.end():]
        constructor_arguments = (
            _split_arguments(_call_arguments(tail, 0)) if tail.startswith("(") else [])
        classes = class_bodies(text)
        if class_name not in classes:
            raise ValueError(f"{factory}: command class {class_name} has no definition")
        body = classes[class_name][0]
        header = re.search(
            rf"\b{class_name}\s*\(([^)]*)\)\s*(?::\s*([^{{]*?))?\s*\{{", body)
        members = {}
        if header:
            names = [
                re.findall(r"\w+", parameter)[-1]
                for parameter in _split_arguments(header.group(1)) if parameter.strip()]
            literals = {}
            local = {}
            for name, value in zip(names, constructor_arguments):
                if value.startswith('"'):
                    literals[name] = _decode_rc_string(value[1:-1])
                elif value in environment:
                    local[name] = environment[value]
            for member, source in re.findall(r"(\w+)\s*\(\s*(\w+)\s*\)", header.group(2) or ""):
                if source in literals:
                    members[member] = literals[source]
            opening = body.find("{", header.end() - 1)
            constructor = body[opening + 1:matching_brace(body, opening)]
            for member, template, name, offset in re.findall(
                    r'snprintf\s*\(\s*(\w+)\s*,[^,]+,\s*"((?:[^"\\]|\\.)*)"\s*,\s*(\w+)'
                    r"(?:\s*\+\s*(\d+))?\s*\)", constructor):
                if name in local:
                    members[member] = _decode_rc_string(template) % (
                        local[name] + int(offset or 0))
        return class_name, body, path, members
    raise ValueError(f"command factory {factory} has no definition")


def _registrations(text, function):
    stripped = extract_engine.strip_comments(text)
    opening, closing, _ = function_span(stripped, function)
    body = stripped[opening + 1:closing]
    # A counted loop that registers one command per number is the same as one
    # registration for each value, so expand it before reading the registrations.
    body = re.sub(
        r"for\s*\(\s*int\s+(\w+)\s*=\s*0\s*;\s*\1\s*<\s*(\d+)\s*;\s*\1\s*\+\+\s*\)\s*\{\s*"
        r"(\w+)\[\1\]\s*=\s*new\s+(\w+CommandClass)\s*\(\s*\1\s*\+\s*(\d+)\s*\)\s*;\s*"
        r"AllCommands\.Add\s*\(\s*\3\[\1\]\s*\)\s*;\s*\}",
        lambda loop: "".join(
            f"AllCommands.Add(new {loop.group(4)}({number + int(loop.group(5))}));"
            for number in range(int(loop.group(2)))),
        body)
    body = re.sub(
        r"for\s*\(\s*int\s+(\w+)\s*=\s*0\s*;\s*\1\s*<\s*(\w+)\s*;\s*\1\s*\+\+\s*\)\s*\{\s*"
        r"(\w+)\[\1\]\s*=\s*(\w+)\s*\(\s*\1\s*\)\s*;\s*"
        r"AllCommands\.Add\s*\(\s*\3\[\1\]\s*\)\s*;\s*\}",
        lambda loop: "".join(
            f"AllCommands.Add({loop.group(4)}({number}));"
            for number in range(_constant(loop.group(2)))),
        body)
    aliases = {}
    for match in re.finditer(
            r"(?:CommandClass\s*\*|CommandClass\s+const\s*\*)\s*(\w+)\s*=\s*"
            r"new\s+(\w+CommandClass)\s*(?:\(([^;()]*)\))?\s*;", body):
        aliases[match.group(1)] = (match.group(2), (match.group(3) or "").strip() or None)

    factories = {}
    for match in re.finditer(
            r"(?:CommandClass\s*\*|CommandClass\s+const\s*\*)\s*(\w+)\s*=\s*"
            r"((?:\w+::)*\w+)\s*\(([^;()]*)\)\s*;", body):
        factories[match.group(1)] = (match.group(2), match.group(3).strip())

    records = []
    for match in re.finditer(r"AllCommands\.Add\s*\(\s*([^;]+?)\s*\)\s*;", body):
        argument = match.group(1).strip()
        direct = re.fullmatch(r"new\s+(\w+CommandClass)\s*(?:\(([^()]*)\))?", argument)
        called = re.fullmatch(r"((?:\w+::)*\w+)\s*\(([^()]*)\)", argument)
        factory = None
        if argument in factories:
            factory = factories[argument]
        elif called and not direct:
            factory = (called.group(1), called.group(2).strip())
        if factory:
            records.append({"class": None, "parameter": None, "alias": argument,
                            "factory": factory[0], "arguments": factory[1]})
            continue
        if direct:
            class_name, parameter = direct.group(1), (direct.group(2) or "").strip() or None
        elif argument in aliases:
            class_name, parameter = aliases[argument]
        else:
            raise ValueError(f"{function}: unsupported AllCommands registration {argument!r}")
        records.append({
            "class": class_name,
            "parameter": parameter,
            "alias": argument if argument in aliases else None,
        })
    return records


def registered_commands(init_text=None, language_text=None):
    raw = read(INIT_SOURCE) if init_text is None else init_text
    stripped = extract_engine.strip_comments(raw)
    resources = language_strings(language_text)
    classes = class_bodies(stripped)
    records = []
    for registration in _registrations(raw, "Init_Commands"):
        members = None
        source = "code/init.cpp"
        if registration.get("factory"):
            class_name, body, path, members = _factory_command(
                registration["factory"], registration["arguments"])
            source = "code/" + path.relative_to(CODE).as_posix()
            parameter = None
        else:
            class_name = registration["class"]
            if class_name not in classes:
                raise ValueError(f"registered command class {class_name} has no definition")
            body, class_position = classes[class_name]
            parameter = registration["parameter"]
        team = None
        if parameter is not None:
            if not parameter.isdigit():
                raise ValueError(f"{class_name}: unsupported constructor argument {parameter!r}")
            team = int(parameter)
        identifier = _method_text(
            class_name, body, "Get_Unique_Name", resources, team, members=members)
        title = _method_text(
            class_name, body, "Get_Display_Name", resources, team, fallback=identifier,
            members=members)
        category = _method_text(
            class_name, body, "Get_Category", resources, team, members=members)
        description = _method_text(
            class_name, body, "Get_Description", resources, team, members=members)
        records.append({
            "id": identifier,
            "route_id": route_id(identifier),
            "kind": "registered",
            "title": title,
            "description": description,
            "category": category,
            "audience": "player",
            "availability": {
                "builds": list(ALL_BUILDS),
            },
            "_provenance": {
                "source": source,
                "class": class_name,
                "guard": None,
            },
        })

    by_id = {}
    by_route = {}
    for record in records:
        if record["id"] in by_id:
            raise ValueError(f"duplicate registered command ID {record['id']!r}")
        if record["route_id"] in by_route:
            raise ValueError(
                f"registered command route collision: {record['id']!r} and "
                f"{by_route[record['route_id']]!r}")
        by_id[record["id"]] = record
        by_route[record["route_id"]] = record["id"]

    # These are forced after KEYBOARD.INI is read. No other binding is a
    # source-defined default, so no other record receives a binding field.
    forced = {"DeleteWaypoint": "Delete", "Options": "Escape"}
    for identifier, key in forced.items():
        if identifier not in by_id:
            raise ValueError(f"forced command {identifier!r} is not registered")
        by_id[identifier]["forced_binding"] = key

    if "SpecialWeapons" in by_id:
        raise ValueError("SpecialWeapons is defined but must remain absent until registered")
    return records


def _guard_map(text):
    stack = []
    result = {}
    for number, line in enumerate(text.splitlines(), 1):
        directive = re.match(r"\s*#\s*(ifdef|ifndef|if|else|elif|endif)\b\s*(.*)", line)
        if directive:
            kind, value = directive.groups()
            value = value.strip()
            if kind == "ifdef":
                stack.append(value)
            elif kind == "ifndef":
                stack.append("!" + value)
            elif kind == "if":
                stack.append(re.sub(r"\s+", " ", value))
            elif kind == "else" and stack:
                stack[-1] = f"else({stack[-1]})"
            elif kind == "elif" and stack:
                stack[-1] = re.sub(r"\s+", " ", value)
            elif kind == "endif" and stack:
                stack.pop()
        result[number] = " && ".join(stack) or None
    return result


def _key_expression(value):
    tokens = re.findall(r"\b(?:KN|VK)_[A-Z0-9_]+\b", value)
    return "+".join(dict.fromkeys(tokens)) if tokens else None


def discover_fixed_sites(code_directory=CODE):
    root = Path(code_directory)
    sites = []
    for path in sorted(candidate for candidate in root.rglob("*")
                       if candidate.is_file() and candidate.suffix.lower() in SOURCE_SUFFIXES):
        relative = path.relative_to(root.parent).as_posix()
        raw = read(path)
        stripped = extract_engine.strip_comments(raw)
        guards = _guard_map(raw)
        source_lines = raw.splitlines()
        spans = ini_inventory.function_spans(stripped)

        def add(position, value):
            expression = _key_expression(value)
            if not expression:
                return
            function = ini_inventory.enclosing_function(spans, position)
            if function is None:
                return
            line = line_number(raw, position)
            sites.append(Site(relative, function, expression, guards[line], line,
                              source_lines[line - 1].strip()))

        def add_branches(value, position):
            cursor = 0
            delimiters = [*re.finditer(r"\|\||&&", value), None]
            for delimiter in delimiters:
                end = len(value) if delimiter is None else delimiter.start()
                branch = value[cursor:end]
                key = re.search(r"\b(?:KN|VK)_[A-Z0-9_]+\b", branch)
                branch_position = position + cursor + (key.start() if key else 0)
                add(branch_position, branch)
                cursor = len(value) if delimiter is None else delimiter.end()

        # Switch dispatch is the common input-handler shape. Scan it throughout
        # the source tree rather than assuming which functions own controls.
        for match in re.finditer(r"\bcase\s+(.+?)\s*:", stripped):
            add(match.start(), match.group(1))

        # Walk balanced conditions so truthy bit tests and keys split across
        # several lines cannot evade the inventory.
        for match in re.finditer(r"\b(?:if|while|for|switch)\s*\(", stripped):
            opening = stripped.find("(", match.start(), match.end())
            closing = matching_parenthesis(stripped, opening)
            add_branches(stripped[opening + 1:closing], opening + 1)

        # Comparisons in return statements and assignments are direct tests too.
        for match in re.finditer(r"^.*\b(?:KN|VK)_[A-Z0-9_]+.*$", stripped, re.M):
            line_text = match.group(0)
            if re.search(r"(?:==|!=|<=|>=|(?<!-)[<>])", line_text):
                add_branches(line_text, match.start())

        # State queries and OS registration calls can consume a key without a
        # comparison. Treat each call as a direct-key site as well.
        for match in DIRECT_KEY_CALLS.finditer(stripped):
            add(match.start(), match.group(1))
    unique = {}
    for site in sites:
        unique.setdefault(site.identity, site)
    return sorted(unique.values(), key=lambda site: (site.file, site.line, site.expression))


def discover_launch_sites(init_text=None):
    raw = read(INIT_SOURCE) if init_text is None else init_text
    stripped = extract_engine.strip_comments(raw)
    opening, closing, _ = function_span(stripped, "Parse_Command_Line")
    body = stripped[opening + 1:closing]
    guards = _guard_map(raw)
    source_lines = raw.splitlines()
    sites = []

    def add(expression, position):
        absolute = opening + 1 + position
        line = line_number(raw, absolute)
        sites.append(Site("code/init.cpp", "Parse_Command_Line", expression,
                          guards[line], line, source_lines[line - 1].strip()))

    for match in re.finditer(r"\bcase\s+(PARM_[A-Z0-9_]+)\s*:", body):
        add("obfuscated:" + match.group(1), match.start())
    for match in re.finditer(r"^.*\b(?:stricmp|strcmp|strstr|memcmp|strnicmp)\s*\(.*$", body, re.M):
        line = match.group(0)
        for literal in re.findall(r'"((?:[^"\\]|\\.)*)"', line):
            value = _decode_rc_string(literal)
            if value.startswith(("-", "/")):
                add("literal:" + value, match.start())
            elif value.lower() == ".map":
                add("pattern:*.MAP", match.start())
    for match in re.finditer(r"\bisdigit\s*\(\s*string\s*\[\s*1\s*\]\s*\)", body):
        add("pattern:-<width>X<height>", match.start())
    for match in re.finditer(r"\bcase\s+'([A-Z])'\s*:", body):
        add("compact:-X" + match.group(1), match.start())

    unique = {}
    for site in sites:
        unique.setdefault(site.identity, site)
    return sorted(unique.values(), key=lambda site: (site.line, site.expression))


def load_manifest(path=MANIFEST):
    candidate = Path(path)
    with candidate.open(encoding="utf-8") as stream:
        data = yaml.safe_load(stream) or {}
    errors = schema_validation.errors_for(
        data, "command-adapters.schema.json", str(candidate))
    if errors:
        raise ValueError("\n".join(errors))
    return data


def _manifest_identity(site):
    return (site["file"], site["function"], site["expression"], site.get("guard"))


def _exclusion_sites(exclusion):
    return [exclusion["site"]] if "site" in exclusion else exclusion["sites"]


def _adjudicate(discovered, records, exclusions, label):
    by_identity = {site.identity: site for site in discovered}
    claimed = {}
    errors = []
    for record in records:
        for site in record["sites"]:
            identity = _manifest_identity(site)
            claimed.setdefault(identity, []).append(record["id"])
    for exclusion in exclusions:
        for site in _exclusion_sites(exclusion):
            identity = _manifest_identity(site)
            claimed.setdefault(identity, []).append("excluded")

    for identity, owners in claimed.items():
        if len(owners) != 1:
            errors.append(f"{label} adapter {identity}: overlapping classifications {owners}")
        if identity not in by_identity:
            errors.append(f"{label} adapter {identity}: stale classification")
    for identity, site in by_identity.items():
        if identity not in claimed:
            errors.append(
                f"{site.source} {site.function}: {site.expression} has no {label} classification. "
                f"Source: {site.context!r}. Add a public adapter or a reasoned exclusion to "
                "manual/data/command-adapters.yaml")
    if errors:
        raise ValueError("\n".join(errors))
    return by_identity


def adapted_commands(manifest=None, code_directory=CODE):
    manifest = load_manifest() if manifest is None else manifest
    fixed_sites = _adjudicate(
        discover_fixed_sites(code_directory), manifest["fixed_controls"],
        manifest["fixed_exclusions"], "fixed-control")
    launch_sites = _adjudicate(
        discover_launch_sites(), manifest["launch_options"],
        manifest["launch_exclusions"], "launch-option")

    def provenance(record, discovered):
        source = discovered[_manifest_identity(record["sites"][0])]
        return {
            "source": source.file,
            "guard": source.guard,
        }

    fixed = []
    for adapter in manifest["fixed_controls"]:
        fixed.append({
            "id": adapter["id"],
            "route_id": route_id(adapter["id"]),
            "kind": "fixed",
            "title": adapter["title"],
            "description": adapter["description"],
            "audience": adapter["audience"],
            "availability": adapter["availability"],
            "bindings": adapter["bindings"],
            "context": adapter["context"],
            "_provenance": provenance(adapter, fixed_sites),
        })
    launch = []
    for adapter in manifest["launch_options"]:
        record = {
            "id": adapter["id"],
            "route_id": route_id(adapter["id"]),
            "kind": "launch",
            "title": adapter["title"],
            "description": adapter["description"],
            "audience": adapter["audience"],
            "availability": adapter["availability"],
            "syntax": adapter["syntax"],
            "_provenance": provenance(adapter, launch_sites),
        }
        if adapter.get("aliases"):
            record["aliases"] = adapter["aliases"]
        launch.append(record)
    return fixed, launch


def build_catalog(manifest=None):
    registered = registered_commands()
    fixed, launch = adapted_commands(manifest)
    records = [*registered, *fixed, *launch]
    ids = [record["id"] for record in records]
    routes = [record["route_id"] for record in records]
    if len(ids) != len(set(ids)):
        raise ValueError("command catalog contains duplicate IDs")
    if len(routes) != len(set(routes)):
        raise ValueError("command catalog contains duplicate routes")
    result = {
        "registered_commands": registered,
        "fixed_controls": fixed,
        "launch_options": launch,
    }
    errors = schema_validation.errors_for(
        result, "generated-commands.schema.json", "generated command catalog")
    if errors:
        raise ValueError("\n".join(errors))
    return result

