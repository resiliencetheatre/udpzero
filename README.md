# udpzero

Zero-Userspace Dynamic UDP Relay.

![Intro picture](img/zero-userspace.excalidraw.png "Introduction")

This project implements a fully working, zero-userspace UDP relay that dynamically 
pairs two clients behind CGNAT and relays UDP traffic between them using only 
kernel-level NAT forwarding via nftables.

A tiny user-space helper runs only once to:

* listen for the first two incoming UDP packets,
* learn each peer’s public (IP,port) as seen through CGNAT,
* and install a minimal nftables NAT table that connects them.

After that, the helper exits and all actual traffic flows entirely inside the 
Linux kernel fast-path, with:

* no proxy process,
* no user-space forwarding,
* no packet copying above kernel space.

This makes the relay extremely fast, lightweight, and transparent—similar to 
a TURN server, but without TURN, without STUN, and without any persistent 
user-space packet handling.

Once the rules are installed, both CGNAT clients can send to the VPS on 
a single UDP port, and the VPS will relay packets between them bidirectionally 
at kernel speed, even if:

* both clients share the same public CGNAT IP,
* their NATs rewrite source ports,
* they cannot accept incoming UDP directly,
* and no prior knowledge of their addresses exists.

This creates a minimal, dependable, and efficient UDP “tunnel” or “bridge” usable for:

* custom real-time protocols (Codec2/Opus/etc.)
* game networking
* peer-to-peer communication across CGNAT
* lightweight VPN-like data channels
* embedded or constrained systems where userspace daemons are unwanted

With only a few nftables rules and a tiny discovery script, you get a dynamic, 
fast, and NAT-friendly UDP relay that requires zero userspace packet processing. 

## Training questions

* Issues with this approach?
* Possibilities?
* Missing functionality to make this usable?
