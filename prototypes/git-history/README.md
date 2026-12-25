# The hub writing Git's history

A test of whether the hub could write a game's Git history, with two invented makers and a
stand-in for the hub. It builds no part of the engine. It needs Node 26, Git and, to push, `gh`
signed in. `<out>` is a new folder outside any repository.

    node hub.mjs --out <out> --rule pause|seconds --branch <name> [--remote <url>] [--seconds 600]
    node check.mjs --out <out>     blame, last bytes, fsck, other cuttings, the rule with no guard
    node upkeep.mjs --out <out>    gc, maintenance and whether upkeep starts by itself
    node kill.mjs --out <new>      commits killed partway
    node folders.mjs --out <new> [--remote <url>]    folders of 2,900, 3,100 and 10,000 files
    node promotions.mjs --out <new> --remote <url>   two snapshots promoted by squash and by merge
    node --test
