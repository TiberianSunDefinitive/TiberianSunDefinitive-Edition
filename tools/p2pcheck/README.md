# Connection check

`p2pcheck.exe` tells two people whether their PCs reach each other directly, without the game.

1. One runs `p2pcheck host` and sends the invite it prints to the other, for example through a chat.
2. The other runs `p2pcheck join <invite>`.
3. Both wait about two and a half minutes. The last line each one prints holds the result and can be passed on.

It asks whether the router may open a port; the port is closed again at the end. The other PC, the
note servers and two public address servers see each PC's internet address. The program prints none.

`p2pcheck servers` tests the list of note servers in `code/p2pservers.h`. Without arguments the
program lists its options. The exit code is 0 for a route found, 1 for none and 2 for an error.

The test `p2pcheck` runs the program on both sides of an emulated pair of routers over 127.x
addresses, with servers of its own. `P2PCHECK_PAIRS=all` makes it run every pair of network types.
