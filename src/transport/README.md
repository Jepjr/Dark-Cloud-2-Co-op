transport: sockets, Steam relay, UPnP, link shaping; includes core, wire; no game header (plan.md 8.1 R5).
- socket.hpp: transport::Endpoint, a copy's link end (design-principles C1, C2, G2): a link table of kMaxPlayers rows named
  by PeerIx arguments, one sender with the link shaping in front, one reader thread that checks every datagram and passes it
  on by its header to the players this copy has routes to. A port range for each copy (PortsOfCopy). An Address is a UDP
  address or a SteamID (Address::Steam): Endpoint::UseSteam gives it a SteamHelper, and the one sender sends a Steam link's
  datagrams through it; what the helper hears comes into the same Handle as a socket's.
- Endpoint::BeatTo (s14-busy-beat; DC1's Keepalive, DCO-883, DCO-896): the reader thread says kBeat, every 20 ms, to each player the lockstep
  names that this copy has said nothing to for 60 ms (a load's rest words are not counted: the beat says that it loads), through SendToPlayers' own body: one sender, no thread more. Heard, and never its game's word.
- Endpoint::SetAnswer, the reader thread's duties: kRest (a busy copy's rest word), kOffer (an arriver served), kLog (the copies'
  logs: session\partner_log.hpp). A log's datagrams (wire::LogKind) are that duty's alone: never queued for the game's thread,
  never counted as heard, so a copy whose frames stopped is as silent as before.
- The queue for the game's thread (s8-seat-asks-hello): 4 MB for what the links bring (kQueueMax), and beside it 64 KB for everyone no link
  row holds (kStrangersMax): full, only a stranger's is dropped. Selftest net, strangers.
- steam.hpp: transport::SteamHelper, the game's end of dc2steam.exe (src\helper): starts it with two anonymous pipes as its
  standard input and output (no other handle inherited), one writer thread with a bounded queue (datagrams past it dropped
  and counted, requests never), one reader thread through wire::pipe::PipeStream; the helper ended when it says what does not
  fit, and after kQuitMs if it will not quit. The game process never loads steam_api64.dll.
- steam_check.hpp: whether Steam can be used, without loading it: dc2steam.exe and steam_api64.dll beside the game, and Steam
  running (the registry's ActiveProcess pid, alive); its Line() is the reason the door shows.
- The door to a friend on another network (s7-internet-door, DC1's netplay_socket.cpp): the Endpoint asks a STUN server from its
  own socket which address the internet sees it at (StunStart, Outside, StrictNat), sends a friend's address the punch that opens this
  side's router (Punch), and sends the joiner's asks out on the home network (LanSearch, LanBroadcast). MayAskOutside, asked by
  StunStart and UpnpStart alone: a copy a test started asks nobody but a mock on this PC. LogText: an address on the internet is
  never written to a log.
- upnp.hpp: the router asked to forward the port while a copy hosts: on by default (the owner, 12-15), netplay_upnp false asks nobody.
- transport.cmake (in src\): the system's socket and registry libraries on the game's link.
- Guards: netlint.py (one socket write, one socket read; one pipe write and one pipe read each side of the helper; one Steam
  send and one Steam receive, in the helper); net-selftest.cpp and steam-selftest.cpp, built by build-selftest.ps1 from core,
  wire and transport alone (the alone-link test) at kMaxPlayers 2, 4 and 8: send, the star's relay, shaping, UPnP on a mock
  router, the door behind two mock routers with a mock STUN server; the check with no Steam, the loopback through a stub helper, the real helper with no Steam. The real-Steam row is
  debug\build\selftest\steam-real.ps1 (the owner's Steam on both PCs; nothing runs it but the owner).
- How a copy is heard (s14-quiet-behind): `StatusTo(copy)` is its link's status, or, of a copy behind a relay (a star's joiner to another), what the datagrams
  naming its players say; `ProbeTo(copy)` goes through the relay by name and that copy's reader thread answers the same way. No wire word of its own.
- steam_door.hpp (s7-steam-join; DC1 SteamGate, NatSteamTick): the way in through Steam friends: the helper run only while a screen wants it, the
  friends hosting, a pick or an invite, the two join codes handed over; play never goes over Steam. A test's copy has no Steam (MayUseSteam).
  Selftest cases door. What two real accounts must show: debug\notes\steam-real-try.md.
- While its copy hosts a room (`TakesFriends`), the reader thread answers a stranger's probe as it answers the hello ask, nothing kept.
