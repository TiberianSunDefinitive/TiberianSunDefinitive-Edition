# Retired. This used to bring the game window to the front and type keys into it, which takes the
# owner's foreground and keyboard. Test runs go through modernization\bench\run_isolated.ps1, and a
# build with SPAWN.INI [Benchmark] Background=yes needs no key presses (see
# modernization\docs\_triage\queue\w2\_rules.md, "Running the game in tests").
import sys
print("keys.py is retired: it would take the owner's foreground and keyboard. Use run_isolated.ps1.")
sys.exit(98)
