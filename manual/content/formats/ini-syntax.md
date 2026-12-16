---
format_id: ini-syntax
title: INI syntax
summary: Defines the section, key, value, and comment syntax accepted by the OpenTS INI parser.
kind: syntax
applies_to:
  - OpenTS INI files
source_files:
  - code/ini.cpp
  - code/ccini.cpp
---

A section begins with `[`, ends at the first `]`, and supplies the section name between them. An assignment uses the first `=` to separate its key from its value. Surrounding whitespace is removed from both parts.

```ini title="example.ini"
[General]
Name=Example ; text after the semicolon is a comment
```

A line beginning with `;` is a comment. A semicolon also starts an inline comment. Lines before the first valid section and assignments with an empty key or value are ignored.

Loading a second file into a database that already holds sections merges the two rather than replacing what is there: a section the database does not carry is added whole, and an assignment repeating a key already present overwrites that key's value.

A file that repeats a section header continues the section it already opened. An assignment repeating a key overwrites the value read earlier and moves the key to the end of its section. A file is therefore read the same way whether it opens a database or merges into one that already holds sections. A repeat within one file is written to the debug log with the file, section and key; a later file overriding an earlier one is not, since that is how the rules files stack.

A line may be any length. A reader that copies a value into fixed storage keeps as much of it as the storage holds, and writes the cut to the debug log once per key.

## Files that share their contents

A file can draw on others through two sections that list file names. The keys on the left only have to differ from each other; the files are taken in the order written.

```ini title="mymod.ini"
[$Inherit]
0=BASE.INI ; a base this file builds on

[$Include]
0=WEAPONS.INI ; read as if pasted in at the end
```

`[$Inherit]` lays a file underneath. A value is taken from it only where the file itself gives none, and where two inherited files give the same value the first one listed counts. `[$Include]` lays a file on top: its values replace those of the file that names it, and of any file included before it.

Both work in every INI file the game reads, maps included, except files the game keeps with their comments in order to write them back, such as the options file. A named file is looked for in the game folder and in the loaded MIX files, and may name further files itself, up to eight deep. Only a plain file name is accepted, without a folder or drive. A file that cannot be found is skipped and written to the debug log.

In a network game the rules and the map are compared between players after the files are put together, so players whose included files differ are told so as they would be for a different rules file.

## Sections that share their keys

A section can name one or more parent sections of the same file, separated by commas.

```ini title="rules.ini"
[HEAVYTANK] ; only a template, not in any type list
Armor=heavy
Speed=5

[MYTANK]
$Inherits=HEAVYTANK,TRACKED
Speed=6
```

A key the section does not give is looked for in the first parent, then in the parents of that parent, and only then in the next one listed. Sections that inherit each other in a circle are searched once each.

Only keys the game asks for by name are found this way. Where the game goes through all keys of a section, as it does for type lists, map objects and briefings, it sees only the section's own. A parent must also be in the same set of files: a map that changes a type cannot name a section that only the rules have.

## Malformed values

A written value is converted by the reader for the kind of value expected. A value the reader cannot convert leaves the setting at its default, and the debug log records the file, section, key and value.

A floating-point number is read from the start of the value, so a value that does not start with a number is malformed. A percent sign anywhere in the value divides the number by 100 after it is read, so `50%` reads as `0.5`.

A point, offset, vector, color or rectangle is a comma-separated list of numbers, two, three or four of them as the key requires. Spaces around the commas are allowed, and anything after the last number is ignored. A value with fewer numbers than the key requires, or with something other than a number where one is expected, is malformed as a whole: no part of it is kept.

An omitted key is never malformed. It reads as its default without a log line.
