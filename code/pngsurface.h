#pragma once

class FileClass;
class Surface;

// Decodes a visual-only PNG file into a 16-bit surface, returning NULL on absence or error.
Surface * Read_PNG_Surface(FileClass & file);
