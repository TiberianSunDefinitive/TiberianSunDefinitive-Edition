"""One-off wiring of the spatial audio module into the OpenTS sources (byte-exact edits)."""
import sys

root = sys.argv[1]


def edit(path, pairs):
    data = open(path, "rb").read()
    for old, new in pairs:
        old = old.encode()
        new = new.encode()
        count = data.count(old)
        if count != 1:
            raise SystemExit("%s: expected 1 match, found %d for %r" % (path, count, old[:50]))
        data = data.replace(old, new)
    open(path, "wb").write(data)


def nl(path):
    return b"\r\n" if b"\r\n" in open(path, "rb").read() else b"\n"


p = root + "/code/CMakeLists.txt"
n = nl(p).decode()
edit(p, [(
    '    "c:/Westwood/SUN/modernization/include"' + n + ')' + n,
    '    "c:/Westwood/SUN/modernization/include"' + n + ')' + n + n +
    '# miniaudio carries the world (spatial) audio. The same definitions apply to the one C file' + n +
    '# that compiles it and to every file that includes its header, so the structs match.' + n +
    'target_include_directories(OpenTS PRIVATE "${CMAKE_SOURCE_DIR}/thirdparty/miniaudio")' + n +
    'target_compile_definitions(OpenTS PRIVATE' + n +
    '    MA_ENABLE_ONLY_SPECIFIC_BACKENDS MA_ENABLE_WASAPI MA_ENABLE_NULL' + n +
    '    MA_NO_ENCODING MA_NO_GENERATION MA_NO_MP3 MA_NO_FLAC)' + n)])

p = root + "/code/startup.cpp"
n = nl(p).decode()
edit(p, [
    ('#include "dsaudio.h"' + n, '#include "dsaudio.h"' + n + '#include "spatialaudio.h"' + n),
    ('		Audio.Init(MainWindow, 16, 0, 22050);' + n,
     '		Audio.Init(MainWindow, 16, 0, 22050);' + n + '		Spatial.Init();' + n),
    ('		ReadyToQuit = 1;' + n + n + '		Audio.End();',
     '		ReadyToQuit = 1;' + n + n + '		Spatial.Shutdown();' + n + '		Audio.End();'),
    ('void Emergency_Exit(void)' + n + '{' + n + '	Audio.End();',
     'void Emergency_Exit(void)' + n + '{' + n + '	Spatial.Shutdown();' + n + '	Audio.End();'),
])

p = root + "/code/conquer.cpp"
n = nl(p).decode()
edit(p, [
    ('#include "dsaudio.h"' + n, '#include "dsaudio.h"' + n + '#include "spatialaudio.h"' + n),
    ('		Audio.Sound_Callback();' + n + '		Theme.AI();' + n + '		Speak_AI();' + n + '	}',
     '		Audio.Sound_Callback();' + n + '		Theme.AI();' + n + '		Speak_AI();' + n +
     '		Spatial.Update();' + n + '	} else {' + n + '		Spatial.Suspend();' + n + '	}'),
])
print("wired")
